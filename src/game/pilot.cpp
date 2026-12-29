#include "pilot.h"
#include <algorithm>
#include <cmath>

namespace ns {

namespace {
vec3 mid(const StageBody& b, int a, int c) { return (b.p[a] + b.p[c]) * 0.5f; }
float signOr0(float v, float dead) { return v > dead ? 1.0f : (v < -dead ? -1.0f : 0.0f); }
}  // namespace

void Pilot::reset() {
    PilotTuning t = tuning;
    *this = Pilot();
    tuning = t;
}

bool Pilot::calibrate(const StageBody& b, float dt) {
    if (!b.valid) return calibrated_;
    vec3 sh = mid(b, LeftShoulder, RightShoulder), hip = mid(b, LeftHip, RightHip);
    float sw = std::max(0.03f, std::fabs(b.p[LeftShoulder].x - b.p[RightShoulder].x));
    float tl = std::max(0.06f, sh.y - hip.y);
    sumCx_ += sh.x * 0.55f + hip.x * 0.45f;
    sumShY_ += sh.y;
    sumSw_ += sw;
    sumTl_ += tl;
    nSamples_++;
    float n = float(nSamples_);
    cx0_ = sumCx_ / n;
    shY0_ = sumShY_ / n;
    sw0_ = sumSw_ / n;
    tl0_ = sumTl_ / n;
    calib_ += dt;
    if (calib_ >= kCalibTime) calibrated_ = true;
    return calibrated_;
}

PilotInput Pilot::update(const StageBody& b, bool tracked, float dt) {
    PilotInput in;
    dt = std::max(dt, 1e-3f);
    time_ += dt;
    rollCool_ = std::max(0.0f, rollCool_ - dt);
    sweepCool_ = std::max(0.0f, sweepCool_ - dt);
    missileCool_ = std::max(0.0f, missileCool_ - dt);
    runHold_ = std::max(0.0f, runHold_ - dt);
    for (Hand& h : hands_) h.cool = std::max(0.0f, h.cool - dt);
    if (!tracked || !b.valid) {
        in.steerY = 0.25f;
        return in;
    }
    if (!calibrated_) calibrate(b, dt);
    const PilotTuning& T = tuning;
    const float sw = sw0_, tl = tl0_;
    vec3 sh = mid(b, LeftShoulder, RightShoulder), hip = mid(b, LeftHip, RightHip);
    const vec3& nose = b.p[Nose];

    // ---- where to fly
    float cx = sh.x * 0.55f + hip.x * 0.45f;
    float dx = (cx - cx0_) / sw;
    float ax = std::fabs(dx);
    ax = ax < T.steerDead ? 0.0f : (ax - T.steerDead);
    in.steerX = clampf(signf(dx) * ax / T.steerRange, -1, 1);
    float dy = (sh.y - shY0_) / tl;
    in.steerY = dy < 0 ? clampf(0.25f + dy / T.crouchRange * 1.25f, -1, 1) : clampf(0.25f + dy / T.climbRange * 0.75f, -1, 1);

    // ---- bank: both arms out like wings
    const vec3 &lw = b.p[LeftWrist], &rw = b.p[RightWrist], &ls = b.p[LeftShoulder], &rs = b.p[RightShoulder];
    bool handsSeen = b.vis[LeftWrist] > 0.35f && b.vis[RightWrist] > 0.35f;
    bool lOut = (ls.x - lw.x) / sw > 0.85f && std::fabs(lw.y - ls.y) < 0.75f * tl;
    bool rOut = (rw.x - rs.x) / sw > 0.85f && std::fabs(rw.y - rs.y) < 0.75f * tl;
    in.armsOut = handsSeen && lOut && rOut;
    if (in.armsOut) {
        float a = std::atan2(rw.y - lw.y, rw.x - lw.x);
        in.bank = clampf(-a / 0.55f, -1, 1);
        if (std::fabs(in.bank) < 0.12f) in.bank = 0;
    }

    // ---- boost: running in place (knees going up and down)
    if (b.vis[LeftKnee] > 0.3f && b.vis[RightKnee] > 0.3f) {
        float kd = (b.p[LeftKnee].y - b.p[RightKnee].y) / tl;
        if (kneeInit_) {
            float v = std::fabs(kd - kneePrev_) / dt;
            runEnergy_ += (std::min(v, 8.0f) - runEnergy_) * std::min(1.0f, dt * 4.0f);
        }
        kneePrev_ = kd;
        kneeInit_ = true;
        if (runEnergy_ > T.runEnergy) runHold_ = 0.35f;
    } else {
        runEnergy_ *= std::exp(-dt * 4.0f);
    }
    in.boost = runHold_ > 0;

    // ---- barrel roll: a quick sideways hop
    if (hipInit_) {
        float v = (hip.x - hipPrev_) / dt / sw;
        hipVel_ += (v - hipVel_) * std::min(1.0f, dt * 12.0f);
        if (std::fabs(hipVel_) > T.rollSpeed && rollCool_ <= 0) {
            in.roll = hipVel_ > 0 ? 1 : -1;
            rollCool_ = 1.0f;
        }
    }
    hipPrev_ = hip.x;
    hipInit_ = true;

    // ---- shield: forearms crossed in front of the chest
    bool crossed = handsSeen && lw.x > sh.x + 0.15f * sw && rw.x < sh.x - 0.15f * sw && lw.y > hip.y + 0.1f * tl &&
                   rw.y > hip.y + 0.1f * tl && lw.y < sh.y + 0.4f * tl && rw.y < sh.y + 0.4f * tl;
    shieldT_ = crossed ? shieldT_ + dt : 0.0f;
    in.shield = shieldT_ > 0.12f;

    // ---- nova: both hands high, then pulled down
    bool raised = handsSeen && lw.y > nose.y + 0.12f * tl && rw.y > nose.y + 0.12f * tl;
    in.handsUp = raised;
    if (raised) {
        raisedT_ += dt;
        sinceRaised_ = 0;
        if (raisedT_ > 0.2f) novaArmed_ = true;
    } else {
        raisedT_ = 0;
        sinceRaised_ += dt;
        if (novaArmed_ && lw.y < sh.y && rw.y < sh.y && sinceRaised_ < 0.8f) {
            in.nova = true;
            novaArmed_ = false;
        }
        if (sinceRaised_ >= 0.8f) novaArmed_ = false;
    }
    in.handsUpTime = raisedT_;

    // ---- hands: punches and sweeps
    int punched[2] = {0, 0};
    bool fwdNow[2] = {false, false};
    for (int s = 0; s < 2; ++s) {
        Hand& h = hands_[s];
        int W = s == 0 ? LeftWrist : RightWrist, S = s == 0 ? LeftShoulder : RightShoulder;
        if (b.vis[W] < 0.4f) {
            h.init = false;
            h.n = 0;
            h.holdT = 0;
            continue;
        }
        const vec3& wr = b.p[W];
        float fwd = -(wr.z - b.p[S].z) / sw;
        vec2 p(wr.x, wr.y);
        if (h.init) {
            vec2 v = (p - h.prev) / dt / sw;
            h.vel = h.vel + (v - h.vel) * std::min(1.0f, dt * 18.0f);
            h.speed = length(h.vel);
        }
        h.prev = p;
        h.init = true;
        // history of how far forward the fist was
        if (h.n == 16) {
            for (int k = 1; k < 16; ++k) { h.fwdHist[k - 1] = h.fwdHist[k]; h.tHist[k - 1] = h.tHist[k]; }
            h.n = 15;
        }
        h.fwdHist[h.n] = fwd;
        h.tHist[h.n] = time_;
        h.n++;
        float minRecent = fwd;
        for (int k = 0; k < h.n; ++k)
            if (time_ - h.tHist[k] < 0.32f) minRecent = std::min(minRecent, h.fwdHist[k]);
        bool inFront = wr.y > hip.y && wr.y < nose.y + 0.3f * tl;
        fwdNow[s] = fwd > T.punchOn && inFront;
        if (!in.shield && fwdNow[s] && minRecent < T.punchFrom && h.cool <= 0) {
            punched[s] = 1;
            h.cool = 0.16f;
            h.lastPunch = time_;
        }
        h.holdT = fwdNow[s] && !in.shield ? h.holdT + dt : 0.0f;
        if (h.holdT > 0.3f) in.laserHold = true;
        // crossing the middle of the body
        int side = int(signOr0(wr.x - sh.x, 0.15f * sw));
        if (side != 0 && h.lastSide != 0 && side != h.lastSide) h.crossT = time_;
        if (side != 0) h.lastSide = side;
    }
    for (int s = 0; s < 2 && !in.shield && sweepCool_ <= 0; ++s) {
        Hand& h = hands_[s];
        if (!h.init) continue;
        const vec3& wr = b.p[s == 0 ? LeftWrist : RightWrist];
        const vec3& other = b.p[s == 0 ? RightWrist : LeftWrist];
        // the other hand stays on its own side (both crossing is the shield)
        bool otherHome = s == 0 ? other.x > sh.x - 0.1f * sw : other.x < sh.x + 0.1f * sw;
        bool atHeight = wr.y > hip.y && wr.y < nose.y + 0.3f * tl;
        if (std::fabs(h.vel.x) > T.sweepSpeed && time_ - h.crossT < 0.25f && atHeight && otherHome) {
            in.sweep = h.vel.x > 0 ? 1 : -1;
            sweepCool_ = 0.9f;
            punched[0] = punched[1] = 0;
        }
    }
    in.lasers = punched[0] + punched[1];
    // both fists forward together: missiles
    if (missileCool_ <= 0 && (punched[0] || punched[1]) && fwdNow[0] && fwdNow[1] &&
        std::fabs(hands_[0].lastPunch - hands_[1].lastPunch) < 0.35f) {
        in.missiles = true;
        missileCool_ = 0.9f;
    }
    return in;
}

}  // namespace ns
