// The App's screens: the 3D scene for each screen, then the menus and HUD.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include "app.h"

namespace ns {

namespace {
const vec4 kWhite(1, 1, 1, 1);
const vec4 kSoft(0.82f, 0.88f, 1.0f, 0.85f);
const vec4 kGold(1.0f, 0.72f, 0.2f, 1);
const vec4 kCyan(0.35f, 0.8f, 1.0f, 1);
const vec4 kPink(1.0f, 0.3f, 0.6f, 1);
const vec4 kGreen(0.4f, 0.9f, 0.5f, 1);
const vec4 kRed(1.0f, 0.35f, 0.3f, 1);
const vec4 kPanel(0.03f, 0.05f, 0.11f, 0.74f);
std::string num(int v) {
    std::string s = std::to_string(v), o;
    int c = 0;
    for (int i = int(s.size()) - 1; i >= 0; --i) {
        o.insert(o.begin(), s[size_t(i)]);
        if (++c % 3 == 0 && i > 0) o.insert(o.begin(), ',');
    }
    return o;
}
std::string fmtI(const char* f, int a) {
    char b[160];
    std::snprintf(b, sizeof(b), f, a);
    return b;
}
S shipName(ShipKind k) { return k == ShipKind::Saqr ? S::ShipSaqr : (k == ShipKind::Noor ? S::ShipNoor : S::ShipRaad); }
S shipClass(ShipKind k) { return k == ShipKind::Saqr ? S::ClassSaqr : (k == ShipKind::Noor ? S::ClassNoor : S::ClassRaad); }
S shipDesc(ShipKind k) { return k == ShipKind::Saqr ? S::DescSaqr : (k == ShipKind::Noor ? S::DescNoor : S::DescRaad); }
vec4 pcol(int i) { return i == 0 ? kGold : kCyan; }
const S kMoveName[9] = {S::MoveFly, S::MoveBank, S::MoveBoost, S::MoveRoll, S::MoveLasers, S::MoveSweep, S::MoveMissiles, S::MoveShield, S::MoveNova};
const S kMoveDesc[9] = {S::MoveFlyDesc, S::MoveBankDesc, S::MoveBoostDesc, S::MoveRollDesc, S::MoveLasersDesc,
                        S::MoveSweepDesc, S::MoveMissilesDesc, S::MoveShieldDesc, S::MoveNovaDesc};
const int kBones[][2] = {{LeftShoulder, RightShoulder}, {LeftShoulder, LeftElbow}, {LeftElbow, LeftWrist}, {RightShoulder, RightElbow},
                         {RightElbow, RightWrist}, {LeftShoulder, LeftHip}, {RightShoulder, RightHip}, {LeftHip, RightHip},
                         {LeftHip, LeftKnee}, {LeftKnee, LeftAnkle}, {RightHip, RightKnee}, {RightKnee, RightAnkle}};
}  // namespace

// ---------------------------------------------------------------- scene
void App::drawScene() {
    renderer_.begin(time_);
    vec3 acc[2] = {accent(0), accent(1)};
    if (screen_ == Screen::Select) {
        float t = time_;
        renderer_.setCamera(vec3(std::sin(t * 0.15f) * 1.5f, 4.8f, 25.0f), vec3(0, -1.6f, 0), 34 * kDeg);
        renderer_.sky(1);
        float padX[3] = {-6.5f, 0.0f, 6.5f};
        vec3 padCol[3];
        for (int k = 0; k < 3; ++k) {
            padCol[k] = vec3(0.25f, 0.45f, 0.8f);
            for (int i = players_ - 1; i >= 0; --i)
                if (int(kinds_[i]) == k) padCol[k] = acc[i] * 1.2f;
        }
        renderer_.hangar(3, padX, padCol);
        for (int k = 0; k < 3; ++k) {
            int who = -1;
            for (int i = players_ - 1; i >= 0; --i)
                if (int(kinds_[i]) == k) who = i;
            float spin = who >= 0 ? t * 0.7f : 0.0f;
            quat r = quat::axisAngle(vec3(0, 1, 0), kPi + 0.6f * (k - 1) * -1.0f + spin) * quat::axisAngle(vec3(1, 0, 0), 0.1f);
            float bob = std::sin(t * 1.5f + k) * 0.12f;
            renderer_.ship(ShipKind(k), vec3(padX[k], 0.3f + bob, 0), r, who >= 0 ? acc[who] : vec3(0.55f, 0.6f, 0.7f),
                           who >= 0 ? 0.5f : 0.0f, 0, who >= 0 ? 1.15f : 0.9f);
        }
    } else {
        // follow the ships, a little behind and above
        vec3 c(0, 0, 0);
        float roll = 0;
        int n = 0;
        for (int i = 0; i < space_.players(); ++i) {
            const Ship& s = space_.ship(i);
            if (!s.active) continue;
            c += s.alive ? s.pos : vec3(s.center, 0, 0);
            roll += s.roll;
            n++;
        }
        if (n) { c = c / float(n); roll /= float(n); }
        float dt = 1.0f / 60;
        camX_ = approach(camX_, c.x, 3.0f, dt);
        camY_ = approach(camY_, c.y, 3.0f, dt);
        camRoll_ = approach(camRoll_, roll, 3.0f, dt);
        float sh = space_.shake();
        vec3 jitter = sh > 0 ? vec3(std::sin(time_ * 63.0f), std::cos(time_ * 51.0f), 0) * sh * 0.25f : vec3(0, 0, 0);
        bool two = space_.players() > 1;
        vec3 eye(camX_ * 0.4f, 2.9f + camY_ * 0.3f + (two ? 1.2f : 0.0f), two ? 18.0f : 12.5f);
        vec3 target(camX_ * 0.55f, camY_ * 0.45f + 0.6f, -40.0f);
        if (screen_ == Screen::Title || screen_ == Screen::HowTo || screen_ == Screen::Settings || screen_ == Screen::Camera) {
            // menus: the ship flies a little above the middle, clear of the cards
            eye = vec3(camX_ * 0.4f, -1.2f + camY_ * 0.3f, 14.0f);
            target = vec3(camX_ * 0.5f, camY_ * 0.4f + 2.2f, -40.0f);
        }
        renderer_.setCamera(eye + jitter, target + jitter, 52 * kDeg, -camRoll_ * 0.12f);
        renderer_.sky(0);
        renderer_.space(space_, time_, acc);
    }
    vec4 flash(0.75f, 0.88f, 1.0f, space_.flash() * 0.45f);
    renderer_.finish(flash);

    ui_.begin(w_, h_);
    switch (screen_) {
        case Screen::Loading: ui_.text(tr(S::AppName), w_ * 0.5f, h_ * 0.5f, 60 * ui_.unit(), kWhite, Align::Center); break;
        case Screen::Title: drawTitle(); break;
        case Screen::Camera: drawCameraNeeded(); break;
        case Screen::HowTo: drawHowTo(); break;
        case Screen::Select: drawSelect(); break;
        case Screen::Calibrate: drawCalibrate(); break;
        case Screen::Play: drawHud(); break;
        case Screen::Pause: drawHud(); drawPause(); break;
        case Screen::Results: drawResults(); break;
        case Screen::Settings: drawSettings(); break;
    }
    drawCursors();
    ui_.end();
}

// ---------------------------------------------------------------- pieces
void App::drawHandIcon(float x, float y, float size, vec4 c) {
    vec4 edge(0, 0, 0, 0.45f * c.w);
    float fw = size * 0.19f;
    float fx[4] = {-0.3f, -0.1f, 0.1f, 0.3f}, fl[4] = {0.42f, 0.52f, 0.5f, 0.4f};
    for (int pass = 0; pass < 2; ++pass) {
        float grow = pass == 0 ? size * 0.07f : 0.0f;
        vec4 col = pass == 0 ? edge : c;
        for (int i = 0; i < 4; ++i)
            ui_.line(x + fx[i] * size, y - size * 0.05f, x + fx[i] * size * 1.1f, y - size * (0.05f + fl[i]), fw + grow * 2, col);
        ui_.line(x - size * 0.32f, y + size * 0.12f, x - size * 0.58f, y - size * 0.1f, fw + grow * 2, col);
        ui_.circle(x, y + size * 0.12f, size * 0.36f + grow, col);
    }
}

void App::drawCursors() {
    float u = ui_.unit();
    for (const auto& c : cursors_) {
        if (!c.active) continue;
        vec4 acc = players_ > 1 && screen_ != Screen::Title && screen_ != Screen::Settings ? pcol(c.owner) : kWhite;
        float r = 30 * u;
        ui_.circle(c.pos.x, c.pos.y, r, vec4(0, 0, 0, 0.25f));
        ui_.ring(c.pos.x, c.pos.y, r, 4 * u, vec4(1, 1, 1, 0.35f));
        int segs = int(c.progress * 32);
        for (int s = 0; s < segs; ++s) {
            float a = -kPi * 0.5f + kTau * (s + 0.5f) / 32;
            ui_.circle(c.pos.x + std::cos(a) * r, c.pos.y + std::sin(a) * r, 3.4f * u, kCyan);
        }
        drawHandIcon(c.pos.x, c.pos.y, 34 * u, vec4(acc.x, acc.y, acc.z, 0.95f));
    }
}

void App::drawFigure(const BodyFrame& b, float x, float y, float w, float h, vec4 c, float width) {
    // picture coordinates (y down); a fixed window around the body so moves
    // keep their size: 0.62 picture heights wide, the whole height tall
    float ia = 4.0f / 3.0f;
    float s = std::min(w / 0.62f, h / 1.0f);
    float cx = x + w * 0.5f, oy = y + (h - s) * 0.5f + 0.05f * s;
    auto P = [&](int k) { return vec2(cx + (b.lm[size_t(k)].x - 0.5f) * ia * s, oy + b.lm[size_t(k)].y * s); };
    for (const auto& bn : kBones) {
        vec2 a = P(bn[0]), bb = P(bn[1]);
        ui_.line(a.x, a.y, bb.x, bb.y, width, c);
    }
    vec2 nose = P(Nose), sh = (P(LeftShoulder) + P(RightShoulder)) * 0.5f;
    float hr = length(P(LeftEar) - P(RightEar)) * 0.75f + width;
    ui_.line(sh.x, sh.y, nose.x, nose.y + hr, width, c);
    ui_.ring(nose.x, nose.y, hr, width * 0.8f, c);
    for (int k : {LeftWrist, RightWrist}) {
        vec2 p = P(k);
        // fists pushed toward the camera look bigger
        float fwd = -(b.lm[size_t(k)].z - b.lm[size_t(k == LeftWrist ? LeftShoulder : RightShoulder)].z) * 8.0f;
        ui_.circle(p.x, p.y, width * (1.3f + clampf(fwd, 0, 1.5f)), kGold);
    }
}

void App::drawStageFigure(const StageBody& b, float x, float y, float w, float h, vec4 c, float width) {
    // stage coordinates: x 0..aspect, y up
    float a = tracker_.aspect();
    float s = std::min(w / a, h);
    float ox = x + (w - s * a) * 0.5f, oy = y + (h - s) * 0.5f;
    auto P = [&](int k) { return vec2(ox + b.p[k].x * s, oy + (1.0f - b.p[k].y) * s); };
    for (const auto& bn : kBones) {
        if (b.vis[bn[0]] < 0.3f || b.vis[bn[1]] < 0.3f) continue;
        vec2 p0 = P(bn[0]), p1 = P(bn[1]);
        ui_.line(p0.x, p0.y, p1.x, p1.y, width, c);
    }
    vec2 nose = P(Nose);
    ui_.ring(nose.x, nose.y, width * 3.0f, width * 0.8f, c);
    for (int k : {LeftWrist, RightWrist})
        if (b.vis[k] > 0.3f) {
            vec2 p = P(k);
            ui_.circle(p.x, p.y, width * 1.5f, kGold);
        }
}

void App::drawBar(float x, float y, float w, float h, float frac, vec4 c, const std::string& label) {
    float u = ui_.unit();
    ui_.panel(x, y, w, h, h * 0.5f, vec4(0.1f, 0.14f, 0.24f, 0.8f));
    if (frac > 0.01f) ui_.panel(x + 2 * u, y + 2 * u, std::max(h - 4 * u, (w - 4 * u) * saturate(frac)), h - 4 * u, (h - 4 * u) * 0.5f, c);
    if (!label.empty()) ui_.text(label, x + 8 * u, y + h * 0.5f, h * 0.55f, vec4(1, 1, 1, 0.9f), Align::Left);
}

// ---------------------------------------------------------------- title
void App::drawTitle() {
    float u = ui_.unit();
    float cx = w_ * 0.5f;
    for (int i = 3; i >= 1; --i) ui_.text(tr(S::AppName), cx, 92 * u, 80 * u, vec4(1.0f, 0.55f, 0.1f, 0.07f * i), Align::Center);
    ui_.text(tr(S::AppName), cx + 4 * u, 96 * u, 78 * u, vec4(0.15f, 0.05f, 0.0f, 0.6f), Align::Center);
    ui_.text(tr(S::AppName), cx, 92 * u, 78 * u, kGold, Align::Center);
    ui_.textShadow(tr(S::Tagline), cx, 150 * u, 28 * u, kSoft, Align::Center);

    float cw = 340 * u, ch = 170 * u, gap = 30 * u;
    float x0 = cx - cw - gap * 0.5f, y0 = h_ - ch - 150 * u;
    for (int i = 0; i < 2; ++i) {
        float x = x0 + i * (cw + gap);
        ui_.panel(x, y0, cw, ch, 22 * u, kPanel);
        ui_.panel(x, y0, cw, 5 * u, 3 * u, pcol(i));
        ui_.text(tr(i == 0 ? S::OnePlayer : S::TwoPlayers), x + cw * 0.5f, y0 + 32 * u, 30 * u, kWhite, Align::Center);
        ui_.paragraph(tr(i == 0 ? S::OnePlayerDesc : S::TwoPlayersDesc), x + cw * 0.5f, y0 + 62 * u, 18 * u, cw - 40 * u, kSoft, Align::Center, 1.3f);
        int best = i == 0 ? records_.solo : records_.team;
        if (best > 0) ui_.text(std::string(tr(S::Best)) + "  " + num(best), x + cw * 0.5f, y0 + ch - 66 * u, 18 * u, kGold, Align::Center);
        if (button(tr(S::Play), x + 50 * u, y0 + ch - 50 * u, cw - 100 * u, 40 * u, true) || tapped(x, y0, cw, ch)) {
            players_ = i + 1;
            if (!platform_->cameraPermission() && !demoBodies_) {
                screen_ = Screen::Camera;
                platform_->requestCameraPermission();
            } else {
                startSelect(i + 1);
            }
        }
    }
    if (button(tr(S::HowToPlay), 30 * u, h_ - 80 * u, 230 * u, 50 * u)) screen_ = Screen::HowTo;
    if (button(tr(S::Settings), 275 * u, h_ - 80 * u, 200 * u, 50 * u)) {
        afterSettings_ = Screen::Title;
        screen_ = Screen::Settings;
    }
    ui_.text(tr(pc_ ? S::PcTip : S::PhoneTip), cx, h_ - 112 * u, 19 * u, vec4(1, 1, 1, 0.75f), Align::Center);
    ui_.text(tr(S::About), w_ - 30 * u, h_ - 55 * u, 16 * u, vec4(1, 1, 1, 0.55f), Align::Right);
    float gy = 205 * u;
    std::string g = tr(S::HowGestures);
    float tw = ui_.measure(g, 18 * u) + 90 * u;
    ui_.panel(cx - tw * 0.5f, gy - 20 * u, tw, 40 * u, 20 * u, vec4(0.1f, 0.3f, 0.55f, 0.55f));
    drawHandIcon(cx - tw * 0.5f + 34 * u, gy + 2 * u, 22 * u, kWhite);
    ui_.text(g, cx + 18 * u, gy, 18 * u, kWhite, Align::Center);
    if (pc_) ui_.text(tr(S::KeysTip), cx, gy + 38 * u, 16 * u, vec4(1, 1, 1, 0.6f), Align::Center);
}

void App::drawCameraNeeded() {
    float u = ui_.unit();
    if (platform_->cameraPermission()) {
        startSelect(players_);
        return;
    }
    ui_.panel(w_ * 0.5f - 380 * u, h_ * 0.5f - 120 * u, 760 * u, 240 * u, 26 * u, kPanel);
    S msg = cameraDenied_ ? (pc_ ? S::CameraBlockedPc : S::CameraBlocked) : (pc_ ? S::CameraNeededPc : S::CameraNeeded);
    ui_.paragraph(tr(msg), w_ * 0.5f, h_ * 0.5f - 70 * u, 26 * u, 680 * u, kWhite, Align::Center);
    if (button(tr(S::Play), w_ * 0.5f - 230 * u, h_ * 0.5f + 40 * u, 220 * u, 56 * u, true)) platform_->requestCameraPermission();
    if (button(tr(S::Back), w_ * 0.5f + 10 * u, h_ * 0.5f + 40 * u, 220 * u, 56 * u)) screen_ = Screen::Title;
}

// ---------------------------------------------------------------- how to play
void App::drawHowTo() {
    float u = ui_.unit();
    ui_.rect(0, 0, float(w_), float(h_), vec4(0.0f, 0.01f, 0.04f, 0.55f));
    ui_.text(tr(S::HowToPlay), w_ * 0.5f, 52 * u, 40 * u, kGold, Align::Center);
    float cw = std::min(400 * u, (w_ - 120 * u) / 3), ch = 166 * u, gx = 22 * u, gy = 12 * u;
    float x0 = (w_ - (3 * cw + 2 * gx)) * 0.5f, y0 = 88 * u;
    for (int i = 0; i < 9; ++i) {
        float x = x0 + (i % 3) * (cw + gx), y = y0 + (i / 3) * (ch + gy);
        bool weapon = i >= 4;
        vec4 acc = weapon ? kGold : kCyan;
        ui_.panel(x, y, cw, ch, 18 * u, kPanel);
        ui_.panel(x, y, cw, 4 * u, 2 * u, acc);
        BodyFrame b = makePose(DemoBrain::showMove(i, time_), 0.5f, time_);
        float fw = ch * 0.95f;
        drawFigure(b, x + 6 * u, y + 6 * u, fw, ch - 12 * u, acc, 4.5f * u);
        float tx = x + fw + 10 * u, tw = cw - fw - 20 * u;
        bool rtl = isRtl();
        ui_.text(tr(kMoveName[i]), rtl ? tx + tw : tx, y + 30 * u, 26 * u, acc, rtl ? Align::Right : Align::Left);
        ui_.text(tr(weapon ? S::Weapon : S::Flight), rtl ? tx + tw : tx, y + 58 * u, 13 * u, vec4(1, 1, 1, 0.55f), rtl ? Align::Right : Align::Left);
        ui_.paragraph(tr(kMoveDesc[i]), rtl ? tx + tw : tx, y + 82 * u, 16 * u, tw, kSoft, rtl ? Align::Right : Align::Left, 1.3f);
    }
    if (button(tr(S::Back), w_ * 0.5f - 120 * u, h_ - 66 * u, 240 * u, 50 * u, true)) screen_ = Screen::Title;
}

// ---------------------------------------------------------------- ship choice
void App::drawSelect() {
    float u = ui_.unit();
    ui_.textShadow(tr(S::ChooseShip), w_ * 0.5f, 56 * u, 40 * u, kGold, Align::Center);
    for (int i = 0; i < players_; ++i) {
        float pw = 440 * u, ph = 292 * u;
        float px = players_ == 1 ? (w_ - pw) * 0.5f : (i == 0 ? 40 * u : w_ - pw - 40 * u), py = h_ - ph - 40 * u;
        vec4 acc = pcol(i);
        ShipKind k = kinds_[i];
        const ShipStats& st = shipStats(k);
        ui_.panel(px, py, pw, ph, 22 * u, kPanel);
        ui_.panel(px, py, pw, 5 * u, 3 * u, acc);
        if (players_ > 1) ui_.text(tr(i == 0 ? S::Player1 : S::Player2), px + pw * 0.5f, py + 26 * u, 18 * u, acc, Align::Center);
        buttonOwner_ = players_ > 1 ? i : -1;
        float ay = py + 40 * u;
        if (!ready_[i] && button("<", px + 18 * u, ay, 70 * u, 56 * u)) kinds_[i] = ShipKind((int(k) + kShipKinds - 1) % kShipKinds);
        if (!ready_[i] && button(">", px + pw - 88 * u, ay, 70 * u, 56 * u)) kinds_[i] = ShipKind((int(k) + 1) % kShipKinds);
        ui_.text(tr(shipName(k)), px + pw * 0.5f, ay + 20 * u, 34 * u, kWhite, Align::Center);
        ui_.text(tr(shipClass(k)), px + pw * 0.5f, ay + 48 * u, 17 * u, acc, Align::Center);
        ui_.text(tr(shipDesc(k)), px + pw * 0.5f, ay + 78 * u, 17 * u, kSoft, Align::Center);
        float bx = px + 30 * u, bw = pw - 60 * u;
        float speed = st.agility / 9.5f, armor = (st.hull + st.shield) / 280.0f, power = (st.laserDamage * 0.5f + st.missiles / 12.0f);
        S labels[3] = {S::StatSpeed, S::StatArmor, S::StatPower};
        float vals[3] = {speed, armor, power};
        for (int s = 0; s < 3; ++s) {
            float y = ay + 100 * u + s * 22 * u;
            ui_.text(tr(labels[s]), bx, y + 8 * u, 15 * u, vec4(1, 1, 1, 0.7f), Align::Left);
            drawBar(bx + 110 * u, y, bw - 110 * u, 15 * u, vals[s], acc, "");
        }
        if (ready_[i]) {
            ui_.panel(px + 60 * u, py + ph - 62 * u, pw - 120 * u, 48 * u, 24 * u, vec4(0.2f, 0.6f, 0.3f, 0.6f));
            ui_.text(players_ > 1 ? tr(S::Waiting) : tr(S::Ready), px + pw * 0.5f, py + ph - 38 * u, 22 * u, kWhite, Align::Center);
        } else if (button(tr(S::Ready), px + 60 * u, py + ph - 62 * u, pw - 120 * u, 48 * u, true)) {
            ready_[i] = true;
        }
        buttonOwner_ = -1;
    }
    ui_.text(tr(S::HoverHint), w_ * 0.5f, 100 * u, 17 * u, vec4(1, 1, 1, 0.6f), Align::Center);
    if (button(tr(S::Back), 30 * u, 30 * u, 150 * u, 50 * u)) screen_ = Screen::Title;
}

// ---------------------------------------------------------------- calibration
void App::drawCalibrate() {
    float u = ui_.unit();
    ui_.rect(0, 0, float(w_), float(h_), vec4(0, 0, 0.02f, 0.35f));
    ui_.textShadow(tr(players_ > 1 ? S::CalibrateTwo : S::Calibrate), w_ * 0.5f, 70 * u, 30 * u, kWhite, Align::Center);
    if (!cameraRunning_ && !demoBodies_) ui_.text(tr(S::CameraStarting), w_ * 0.5f, 110 * u, 20 * u, kSoft, Align::Center);
    for (int i = 0; i < players_; ++i) {
        float pw = 380 * u, ph = 420 * u;
        float px = players_ == 1 ? (w_ - pw) * 0.5f : w_ * 0.5f + (i == 0 ? -pw - 30 * u : 30 * u), py = 140 * u;
        vec4 acc = pcol(i);
        ui_.panel(px, py, pw, ph, 22 * u, kPanel);
        ui_.panel(px, py, pw, 5 * u, 3 * u, acc);
        if (players_ > 1) ui_.text(tr(i == 0 ? S::Player1 : S::Player2), px + pw * 0.5f, py + 28 * u, 20 * u, acc, Align::Center);
        bool seen = demoBodies_ || tracker_.tracked(i);
        if (seen) {
            const StageBody& b = (demoBodies_ ? tracker_ : tracker_).body(i);
            // centre this player's figure in the panel
            StageBody c = b;
            float mx = (b.p[LeftHip].x + b.p[RightHip].x) * 0.5f;
            for (auto& p : c.p) p.x = p.x - mx + tracker_.aspect() * 0.5f;
            drawStageFigure(c, px + 20 * u, py + 46 * u, pw - 40 * u, ph - 130 * u, acc, 5 * u);
        } else {
            ui_.paragraph(tr(S::StepIntoView), px + pw * 0.5f, py + ph * 0.4f, 26 * u, pw - 40 * u, kSoft, Align::Center);
        }
        float k = pilots_[i].calibrationProgress();
        ui_.text(tr(k >= 1 ? S::CalibrateDone : S::CalibrateHold), px + pw * 0.5f, py + ph - 62 * u, 22 * u, k >= 1 ? kGreen : kWhite, Align::Center);
        drawBar(px + 40 * u, py + ph - 40 * u, pw - 80 * u, 16 * u, k, k >= 1 ? kGreen : acc, "");
    }
    if (button(tr(S::Back), 30 * u, 30 * u, 150 * u, 50 * u)) screen_ = Screen::Title;
}

// ---------------------------------------------------------------- HUD
void App::drawHud() {
    float u = ui_.unit();
    bool two = players_ > 1;
    // targets the next missile salvo would lock, and each ship's aim
    for (int i = 0; i < players_; ++i) {
        const Ship& s = space_.ship(i);
        if (!s.alive) continue;
        vec4 acc = pcol(i);
        if (s.missiles >= 1) {
            for (int id : space_.lockTargets(i)) {
                const Enemy* e = space_.enemyById(id);
                if (!e) continue;
                vec3 p = renderer_.project(e->pos);
                if (p.z <= 0) continue;
                float r = clampf(e->radius * 900.0f / p.z * u, 16 * u, 90 * u);
                float l = r * 0.4f;
                vec4 c(kPink.x, kPink.y, kPink.z, 0.85f);
                for (int sx = -1; sx <= 1; sx += 2)
                    for (int sy = -1; sy <= 1; sy += 2) {
                        float x = p.x + sx * r, y = p.y + sy * r;
                        ui_.line(x, y, x - sx * l, y, 3 * u, c);
                        ui_.line(x, y, x, y - sy * l, 3 * u, c);
                    }
            }
        }
        vec3 aim = renderer_.project(s.pos + vec3(0, 0, -45));
        if (aim.z > 0) {
            ui_.ring(aim.x, aim.y, 16 * u, 2.5f * u, vec4(acc.x, acc.y, acc.z, 0.8f));
            ui_.circle(aim.x, aim.y, 2.5f * u, acc);
        }
    }
    // popups
    for (const auto& p : space_.popups()) {
        vec3 s = renderer_.project(p.pos);
        if (s.z <= 0) continue;
        float age = p.maxLife - p.life;
        float pop = age < 0.12f ? 1.0f + (0.12f - age) / 0.12f * 0.5f : 1.0f;
        float a = saturate(p.life / 0.35f);
        float size = 28 * u * p.scale * pop;
        ui_.text(p.text, s.x + 2 * u, s.y + 2 * u, size, vec4(0, 0, 0, 0.5f * a), Align::Center);
        ui_.text(p.text, s.x, s.y, size, vec4(p.color.x, p.color.y, p.color.z, a), Align::Center);
    }
    // player panels
    for (int i = 0; i < players_; ++i) {
        const Ship& s = space_.ship(i);
        const ShipStats& st = shipStats(s.kind);
        vec4 acc = pcol(i);
        float pw = 330 * u, ph = 150 * u;
        float px = i == 0 ? 24 * u : w_ - pw - 24 * u, py = 20 * u;
        ui_.panel(px, py, pw, ph, 20 * u, kPanel);
        ui_.panel(px, py, pw, 4 * u, 2 * u, acc);
        std::string name = two ? std::string(tr(i == 0 ? S::Player1 : S::Player2)) + "  " + tr(shipName(s.kind)) : tr(S::Score);
        ui_.text(name, px + 20 * u, py + 22 * u, 16 * u, acc, Align::Left);
        ui_.text(num(s.score), px + 20 * u, py + 54 * u, 38 * u, kWhite, Align::Left);
        // lives as small ships
        for (int l = 0; l < kLives; ++l) {
            float lx = px + pw - 24 * u - l * 24 * u, ly = py + 26 * u;
            vec4 c = l < s.lives ? acc : vec4(1, 1, 1, 0.15f);
            ui_.tri(vec2(lx, ly - 9 * u), vec2(lx - 9 * u, ly + 8 * u), vec2(lx + 9 * u, ly + 8 * u), c);
        }
        float bw = pw - 40 * u;
        drawBar(px + 20 * u, py + 80 * u, bw, 16 * u, s.hull / st.hull, s.hull / st.hull < 0.3f ? kRed : kGreen, tr(S::Hull));
        drawBar(px + 20 * u, py + 100 * u, bw * 0.62f, 16 * u, s.shield / st.shield, kCyan, tr(S::Shield));
        bool novaFull = s.nova >= 1.0f;
        vec4 nc = novaFull ? vec4(0.6f, 0.9f, 1.0f, 0.7f + 0.3f * std::sin(time_ * 8.0f)) : vec4(0.45f, 0.55f, 1.0f, 1);
        drawBar(px + 20 * u, py + 120 * u, bw * 0.62f, 16 * u, s.nova, nc, tr(S::NovaCharge));
        // missiles ready
        for (int m = 0; m < st.missiles; ++m) {
            float mx = px + 20 * u + bw * 0.66f + m * 18 * u, my = py + 108 * u;
            vec4 c = m < int(s.missiles) ? kPink : vec4(1, 1, 1, 0.15f);
            ui_.panel(mx, my, 10 * u, 26 * u, 4 * u, c);
        }
        if (!s.alive) {
            S msg = s.lives > 0 ? S::Respawning : S::OutOfLives;
            ui_.panel(px, py + ph + 8 * u, pw, 40 * u, 20 * u, vec4(0.3f, 0.05f, 0.05f, 0.7f));
            ui_.text(tr(msg), px + pw * 0.5f, py + ph + 28 * u, 18 * u, kWhite, Align::Center);
        } else if (novaFull) {
            ui_.text(tr(S::NovaReady), px + pw * 0.5f, py + ph + 22 * u, 16 * u, nc, Align::Center);
        }
    }
    // wave / team score
    {
        float cw = 220 * u;
        ui_.panel(w_ * 0.5f - cw * 0.5f, 20 * u, cw, two ? 84 * u : 56 * u, 18 * u, kPanel);
        ui_.text(fmtI(tr(S::WaveFmt), std::max(1, space_.wave())), w_ * 0.5f, 48 * u, 24 * u, kWhite, Align::Center);
        if (two) ui_.text(std::string(tr(S::Team)) + " " + num(space_.teamScore()), w_ * 0.5f, 82 * u, 20 * u, kGold, Align::Center);
    }
    // carrier health
    for (const auto& e : space_.enemies()) {
        if (e.kind != EnemyKind::Carrier) continue;
        float bw = 520 * u;
        drawBar(w_ * 0.5f - bw * 0.5f, 118 * u, bw, 18 * u, e.hp / e.maxHp, kPink, "");
        break;
    }
    // wave banner
    if (space_.waveBanner() > 0 && space_.countdown() <= 0) {
        float a = saturate(space_.waveBanner() / 0.5f) * saturate((2.2f - space_.waveBanner()) / 0.3f);
        std::string t = space_.carrierWave() ? tr(S::CarrierWarn) : fmtI(tr(S::WaveFmt), space_.wave());
        ui_.text(t, w_ * 0.5f + 3 * u, h_ * 0.32f + 3 * u, 64 * u, vec4(0, 0, 0, 0.5f * a), Align::Center);
        ui_.text(t, w_ * 0.5f, h_ * 0.32f, 64 * u, space_.carrierWave() ? vec4(kPink.x, kPink.y, kPink.z, a) : vec4(kGold.x, kGold.y, kGold.z, a), Align::Center);
    }
    // countdown
    if (space_.countdown() > 0) {
        int n = int(std::ceil(space_.countdown()));
        float f = space_.countdown() - std::floor(space_.countdown());
        std::string t = std::to_string(n);
        ui_.text(t, w_ * 0.5f + 6 * u, h_ * 0.45f + 6 * u, 160 * u * (1.0f + f * 0.5f), vec4(0, 0, 0, 0.5f), Align::Center);
        ui_.text(t, w_ * 0.5f, h_ * 0.45f, 160 * u * (1.0f + f * 0.5f), kGold, Align::Center);
    } else if (space_.elapsed() < 0.8f) {
        ui_.text(tr(S::Go), w_ * 0.5f, h_ * 0.45f, 140 * u, vec4(kGold.x, kGold.y, kGold.z, 1 - space_.elapsed() / 0.8f), Align::Center);
    }
    // weapons and their moves
    {
        S names[5] = {S::MoveLasers, S::MoveSweep, S::MoveMissiles, S::MoveShield, S::MoveNova};
        int move[5] = {4, 5, 6, 7, 8};
        float cw = 150 * u, ch = 104 * u, gap = 10 * u;
        float x0 = w_ * 0.5f - (5 * cw + 4 * gap) * 0.5f, y0 = h_ - ch - 18 * u;
        for (int k = 0; k < 5; ++k) {
            float x = x0 + k * (cw + gap);
            float fl = 0;
            bool ready = true;
            for (int i = 0; i < players_; ++i) {
                const Ship& s = space_.ship(i);
                fl = std::max(fl, s.weaponFlash[k]);
                if (k == 2 && s.missiles < 1) ready = false;
                if (k == 4 && s.nova < 1) ready = false;
                if (k == 3 && s.shieldOn) fl = 1;
            }
            vec4 edge = fl > 0 ? kGold : vec4(0.35f, 0.5f, 0.75f, 0.5f);
            ui_.panel(x - 2 * u, y0 - 2 * u, cw + 4 * u, ch + 4 * u, 16 * u, vec4(edge.x, edge.y, edge.z, 0.25f + 0.6f * fl));
            ui_.panel(x, y0, cw, ch, 14 * u, vec4(0.03f, 0.05f, 0.11f, ready ? 0.8f : 0.55f));
            BodyFrame b = makePose(DemoBrain::showMove(move[k], time_ + k), 0.5f, time_);
            drawFigure(b, x + 4 * u, y0 + 4 * u, ch * 0.62f, ch - 8 * u, fl > 0 ? kGold : vec4(0.5f, 0.75f, 1.0f, ready ? 0.9f : 0.35f), 2.6f * u);
            ui_.paragraph(tr(names[k]), x + ch * 0.62f + (cw - ch * 0.62f) * 0.5f, y0 + ch * 0.38f, 15 * u, cw - ch * 0.62f - 4 * u,
                          ready ? kWhite : vec4(1, 1, 1, 0.4f), Align::Center, 1.15f);
        }
    }
    // the players as the camera sees them
    {
        float bw = 210 * u, bh = 158 * u, bx = 20 * u, by = h_ - bh - 18 * u;
        ui_.panel(bx, by, bw, bh, 16 * u, vec4(0.02f, 0.04f, 0.09f, 0.75f));
        bool any = false;
        for (int i = 0; i < players_; ++i) {
            if (!tracker_.tracked(i) && !demoBodies_) continue;
            any = true;
            drawStageFigure(tracker_.body(i), bx + 6 * u, by + 20 * u, bw - 12 * u, bh - 26 * u, pcol(i), 3.0f * u);
        }
        ui_.circle(bx + 16 * u, by + 14 * u, 5 * u, any ? kGreen : kRed);
        ui_.text(tr(any ? S::Tracked : S::NotTracked), bx + 28 * u, by + 14 * u, 13 * u, vec4(1, 1, 1, 0.8f), Align::Left);
    }
    if (pauseHold_ > 0.3f) {
        float k = saturate((pauseHold_ - 0.3f) / 1.4f);
        ui_.panel(w_ * 0.5f - 200 * u, 150 * u, 400 * u, 44 * u, 22 * u, vec4(0, 0, 0, 0.55f));
        ui_.panel(w_ * 0.5f - 200 * u, 150 * u, 400 * u * k, 44 * u, 22 * u, vec4(1.0f, 0.75f, 0.2f, 0.5f));
        ui_.text(tr(S::HoldToPause), w_ * 0.5f, 172 * u, 19 * u, kWhite, Align::Center);
    }
    // pause button
    float pb = 56 * u;
    float px = w_ - pb - 24 * u, py = two ? 200 * u : 184 * u;
    ui_.panel(px, py, pb, pb, 16 * u, vec4(1, 1, 1, 0.12f));
    ui_.rect(px + pb * 0.33f, py + pb * 0.28f, pb * 0.1f, pb * 0.44f, kWhite);
    ui_.rect(px + pb * 0.57f, py + pb * 0.28f, pb * 0.1f, pb * 0.44f, kWhite);
    if (screen_ == Screen::Play && tapped(px - 20 * u, py - 20 * u, pb + 40 * u, pb + 40 * u)) {
        click();
        screen_ = Screen::Pause;
        audio_.setMusic(false);
    }
}

void App::drawPause() {
    float u = ui_.unit();
    ui_.rect(0, 0, float(w_), float(h_), vec4(0, 0, 0, 0.45f));
    float pw = 420 * u, ph = 330 * u, x = (w_ - pw) * 0.5f, y = (h_ - ph) * 0.5f;
    ui_.panel(x, y, pw, ph, 26 * u, kPanel);
    ui_.text(tr(S::Paused), w_ * 0.5f, y + 46 * u, 36 * u, kWhite, Align::Center);
    if (button(tr(S::Resume), x + 40 * u, y + 90 * u, pw - 80 * u, 58 * u, true)) {
        screen_ = Screen::Play;
        audio_.setMusic(settings_.music);
    }
    if (button(tr(S::Restart), x + 40 * u, y + 160 * u, pw - 80 * u, 58 * u)) beginGame();
    if (button(tr(S::MainMenu), x + 40 * u, y + 230 * u, pw - 80 * u, 58 * u)) {
        space_.stop();
        screen_ = Screen::Title;
    }
}

void App::drawResults() {
    float u = ui_.unit();
    bool two = players_ > 1;
    float pw = two ? 860 * u : 560 * u, ph = 470 * u;
    float x = (w_ - pw) * 0.5f, y = (h_ - ph) * 0.5f - 20 * u;
    ui_.panel(x, y, pw, ph, 28 * u, vec4(0.03f, 0.04f, 0.09f, 0.88f));
    float pulse = 1.0f + 0.04f * std::sin(time_ * 4.0f);
    ui_.text(tr(S::GameOver), w_ * 0.5f, y + 50 * u, 44 * u * pulse, kGold, Align::Center);
    if (two) ui_.text(std::string(tr(S::Team)) + "  " + num(space_.teamScore()), w_ * 0.5f, y + 96 * u, 26 * u, kWhite, Align::Center);
    if (newRecord_) ui_.text(tr(S::NewRecord), w_ * 0.5f, y + (two ? 124 : 96) * u, 22 * u, kGold, Align::Center);
    auto stats = [&](int i, float cx) {
        const Ship& s = space_.ship(i);
        vec4 acc = pcol(i);
        float top = y + (two ? 150 : 120) * u;
        ui_.text(two ? std::string(tr(i == 0 ? S::Player1 : S::Player2)) + "  " + tr(shipName(s.kind)) : std::string(tr(shipName(s.kind))), cx, top, 22 * u, acc, Align::Center);
        ui_.text(num(s.score), cx, top + 52 * u, 58 * u, kWhite, Align::Center);
        int acc100 = s.shots > 0 ? std::min(100, int(std::round(100.0f * s.hits / std::max(1, s.shots * 2)))) : 0;
        S labels[4] = {S::Kills, S::BestCombo, S::Accuracy, S::WavesCleared};
        std::string vals[4] = {std::to_string(s.kills), std::to_string(s.bestCombo), std::to_string(acc100) + "%", std::to_string(std::max(0, space_.wave() - 1))};
        for (int k = 0; k < 4; ++k) {
            float ly = top + 104 * u + k * 28 * u;
            ui_.text(tr(labels[k]), cx - 150 * u, ly, 18 * u, kSoft, Align::Left);
            ui_.text(vals[k], cx + 150 * u, ly, 18 * u, kWhite, Align::Right);
        }
    };
    if (two) {
        stats(0, w_ * 0.5f - pw * 0.25f);
        stats(1, w_ * 0.5f + pw * 0.25f);
    } else {
        stats(0, w_ * 0.5f);
    }
    float bw = 240 * u;
    if (button(tr(S::Restart), w_ * 0.5f - bw - 12 * u, y + ph - 82 * u, bw, 58 * u, true)) beginGame();
    if (button(tr(S::MainMenu), w_ * 0.5f + 12 * u, y + ph - 82 * u, bw, 58 * u)) {
        space_.stop();
        screen_ = Screen::Title;
    }
    ui_.text(tr(S::TapToContinue), w_ * 0.5f, y + ph + 30 * u, 18 * u, vec4(1, 1, 1, 0.6f), Align::Center);
}

void App::drawSettings() {
    float u = ui_.unit();
    float pw = 760 * u, ph = 560 * u, x = (w_ - pw) * 0.5f, y = (h_ - ph) * 0.5f;
    ui_.rect(0, 0, float(w_), float(h_), vec4(0, 0, 0, 0.35f));
    ui_.panel(x, y, pw, ph, 28 * u, vec4(0.03f, 0.04f, 0.09f, 0.9f));
    ui_.text(tr(S::Settings), w_ * 0.5f, y + 44 * u, 34 * u, kWhite, Align::Center);
    float rowY = y + 86 * u, rowH = 60 * u;
    auto row = [&](S label, const std::string& value) {
        ui_.text(tr(label), x + 40 * u, rowY + rowH * 0.5f, 22 * u, kSoft, Align::Left);
        bool hit = button(value, x + pw - 300 * u, rowY + 6 * u, 260 * u, rowH - 12 * u);
        rowY += rowH;
        return hit;
    };
    if (row(S::Language, tr(S::LanguageName))) {
        settings_.lang = settings_.lang == Lang::English ? Lang::Arabic : Lang::English;
        setLanguage(settings_.lang);
    }
    if (row(S::Sound, std::to_string(int(std::round(settings_.volume * 100))) + "%")) {
        settings_.volume = settings_.volume >= 0.99f ? 0.0f : std::min(1.0f, settings_.volume + 0.2f);
        audio_.setMasterVolume(settings_.volume);
    }
    if (row(S::Music, tr(settings_.music ? S::On : S::Off))) settings_.music = !settings_.music;
    if (row(S::Vibration, tr(settings_.vibration ? S::On : S::Off))) settings_.vibration = !settings_.vibration;
    if (row(S::Tracking, tr(settings_.accurate ? S::TrackAccurate : S::TrackFast))) settings_.accurate = !settings_.accurate;
    S q = settings_.quality == Quality::Auto ? S::GfxAuto : (settings_.quality == Quality::High ? S::GfxHigh : S::GfxLow);
    if (row(S::Graphics, tr(q))) {
        settings_.quality = Quality((int(settings_.quality) + 1) % 3);
        renderer_.setQuality(settings_.quality);
    }
    if (button(tr(S::Back), w_ * 0.5f - 120 * u, y + ph - 76 * u, 240 * u, 56 * u, true)) {
        saveSettings();
        screen_ = afterSettings_;
    }
}

}  // namespace ns
