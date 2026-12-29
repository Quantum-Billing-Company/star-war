#include "demo.h"
#include <algorithm>
#include <cmath>
#include "space.h"

namespace ns {

namespace {
// Body sizes in picture heights.
constexpr float kSh = 0.085f;   // half shoulder width
constexpr float kSw = 0.17f;    // shoulder width
constexpr float kTl = 0.265f;   // shoulders to hips
}  // namespace

BodyFrame makePose(const PoseIntent& in, float cx, float t, float scale, float ia) {
    BodyFrame b;
    // offsets in picture heights around the body centre; x to the player's
    // left is negative (the picture is mirrored)
    struct P { float x, y, z; };
    P pt[kLandmarks];
    float breathe = std::sin(t * 1.7f) * 0.003f;
    float drop = in.crouch * 0.42f * kTl - in.rise * 0.10f * kTl;
    float shift = in.lean * 1.05f * kSw + in.hop * kSw;
    float tiltTorso = in.lean * 0.25f * kSw;
    auto upper = [&](float x, float y, float z) { return P{x + shift + tiltTorso, y + drop + breathe, z}; };
    auto lower = [&](float x, float y, float z) { return P{x + shift, y, z}; };
    pt[Nose] = upper(0, 0.165f, -0.07f);
    pt[LeftEyeInner] = upper(-0.009f, 0.152f, -0.06f);
    pt[LeftEye] = upper(-0.016f, 0.151f, -0.06f);
    pt[LeftEyeOuter] = upper(-0.022f, 0.152f, -0.055f);
    pt[RightEyeInner] = upper(0.009f, 0.152f, -0.06f);
    pt[RightEye] = upper(0.016f, 0.151f, -0.06f);
    pt[RightEyeOuter] = upper(0.022f, 0.152f, -0.055f);
    pt[LeftEar] = upper(-0.036f, 0.16f, -0.01f);
    pt[RightEar] = upper(0.036f, 0.16f, -0.01f);
    pt[MouthLeft] = upper(-0.012f, 0.19f, -0.06f);
    pt[MouthRight] = upper(0.012f, 0.19f, -0.06f);
    pt[LeftShoulder] = upper(-kSh, 0.285f, 0.0f);
    pt[RightShoulder] = upper(kSh, 0.285f, 0.0f);
    float hipDrop = drop * 0.85f;
    pt[LeftHip] = P{-0.055f + shift, 0.55f + hipDrop, 0.0f};
    pt[RightHip] = P{0.055f + shift, 0.55f + hipDrop, 0.0f};
    // legs
    float kneeOut = in.crouch * 0.03f;
    float lk = 0, rk = 0;
    if (in.run) {
        lk = std::max(0.0f, std::sin(t * 9.0f)) * 0.09f;
        rk = std::max(0.0f, -std::sin(t * 9.0f)) * 0.09f;
    }
    float footLift = in.rise * 0.015f;
    pt[LeftKnee] = lower(-0.06f - kneeOut, 0.72f + hipDrop * 0.5f - lk, -0.02f - lk * 0.5f);
    pt[RightKnee] = lower(0.06f + kneeOut, 0.72f + hipDrop * 0.5f - rk, -0.02f - rk * 0.5f);
    pt[LeftAnkle] = lower(-0.06f, 0.89f - lk * 0.7f - footLift, 0.0f);
    pt[RightAnkle] = lower(0.06f, 0.89f - rk * 0.7f - footLift, 0.0f);
    pt[LeftHeel] = lower(-0.062f, 0.905f - lk * 0.7f - footLift * 1.5f, 0.02f);
    pt[RightHeel] = lower(0.062f, 0.905f - rk * 0.7f - footLift * 1.5f, 0.02f);
    pt[LeftFootIndex] = lower(-0.07f, 0.915f - lk * 0.7f, -0.04f);
    pt[RightFootIndex] = lower(0.07f, 0.915f - rk * 0.7f, -0.04f);

    // arms
    for (int s = 0; s < 2; ++s) {
        float sx = s == 0 ? -1.0f : 1.0f;
        const P& sh = pt[s == 0 ? LeftShoulder : RightShoulder];
        P el{sh.x + sx * 0.02f, sh.y + 0.13f, 0.0f}, wr{sh.x + sx * 0.03f, sh.y + 0.26f, -0.01f};
        float pu = in.punch[s];
        if (in.handsUp > 0) {
            float h = in.handsUp;
            P up{sh.x + sx * 0.03f, pt[Nose].y - 0.17f, -0.02f};
            P upE{sh.x + sx * 0.06f, sh.y - 0.09f, -0.01f};
            wr = P{wr.x + (up.x - wr.x) * h, wr.y + (up.y - wr.y) * h, wr.z};
            el = P{el.x + (upE.x - el.x) * h, el.y + (upE.y - el.y) * h, el.z};
        } else if (in.shield) {
            float cx2 = (pt[LeftShoulder].x + pt[RightShoulder].x) * 0.5f;
            wr = P{cx2 - sx * 0.045f, sh.y + 0.1f, -0.5f * kSw};
            el = P{sh.x + sx * 0.035f, sh.y + 0.15f, -0.2f * kSw};
        } else if (in.armsOut) {
            float ty = in.tilt * 0.11f * sx;
            wr = P{sh.x + sx * 0.24f, sh.y + ty, 0.0f};
            el = P{sh.x + sx * 0.12f, sh.y + ty * 0.5f, 0.0f};
        } else if (in.sweepHand == s) {
            // from far out on its own side to across the body
            float k = in.sweepT;
            float x0 = sh.x + sx * 0.2f, x1 = (pt[LeftShoulder].x + pt[RightShoulder].x) * 0.5f - sx * 0.16f;
            wr = P{x0 + (x1 - x0) * k, sh.y + 0.05f, -0.3f * kSw};
            el = P{sh.x + (wr.x - sh.x) * 0.5f, sh.y + 0.08f, -0.15f * kSw};
        } else {
            // guard: fists in front of the chest, ready to punch
            float cx2 = (pt[LeftShoulder].x + pt[RightShoulder].x) * 0.5f;
            P guard{sh.x + (cx2 - sh.x) * 0.35f, sh.y + 0.08f, -0.35f * kSw};
            P guardE{sh.x + sx * 0.035f, sh.y + 0.15f, -0.05f};
            P punchW{sh.x + (cx2 - sh.x) * 0.3f, sh.y + 0.05f, -1.45f * kSw};
            P punchE{sh.x + (cx2 - sh.x) * 0.1f, sh.y + 0.03f, -0.75f * kSw};
            wr = P{guard.x + (punchW.x - guard.x) * pu, guard.y + (punchW.y - guard.y) * pu, guard.z + (punchW.z - guard.z) * pu};
            el = P{guardE.x + (punchE.x - guardE.x) * pu, guardE.y + (punchE.y - guardE.y) * pu, guardE.z + (punchE.z - guardE.z) * pu};
        }
        int E = s == 0 ? LeftElbow : RightElbow, W = s == 0 ? LeftWrist : RightWrist;
        pt[E] = el;
        pt[W] = wr;
        float dx = wr.x - el.x, dy = wr.y - el.y;
        float l = std::max(1e-4f, std::sqrt(dx * dx + dy * dy));
        dx /= l;
        dy /= l;
        pt[s == 0 ? LeftIndex : RightIndex] = P{wr.x + dx * 0.04f, wr.y + dy * 0.04f, wr.z - 0.01f};
        pt[s == 0 ? LeftPinky : RightPinky] = P{wr.x + dx * 0.03f + 0.006f * sx, wr.y + dy * 0.03f, wr.z};
        pt[s == 0 ? LeftThumb : RightThumb] = P{wr.x + dx * 0.02f - 0.008f * sx, wr.y + dy * 0.02f, wr.z - 0.01f};
    }
    // picture coordinates; z in picture widths like MediaPipe
    float foot = 0.92f;
    for (int k = 0; k < kLandmarks; ++k) {
        float y = foot - (foot - pt[k].y) * scale;
        b.lm[size_t(k)].x = cx + pt[k].x * scale / ia;
        b.lm[size_t(k)].y = y;
        b.lm[size_t(k)].z = pt[k].z * scale / ia;
        b.lm[size_t(k)].vis = 0.97f;
    }
    return b;
}

void DemoBrain::reset(uint32_t seed) {
    *this = DemoBrain();
    rng_ = seed * 2654435761u + 1;
}

float DemoBrain::frand() {
    rng_ = rng_ * 1664525u + 1013904223u;
    return float(rng_ >> 8) / 16777216.0f;
}

PoseIntent DemoBrain::think(const Space& s, int player, float dt) {
    PoseIntent in;
    t_ += dt;
    const Ship& me = s.ship(player);
    // aim at the nearest enemy ahead
    const Enemy* best = nullptr;
    float bd = 1e9f;
    int ahead = 0;
    for (const auto& e : s.enemies()) {
        if (e.pos.z > -12 || e.pos.z < -200) continue;
        ahead++;
        float d = std::fabs(e.pos.x - me.pos.x) + std::fabs(e.pos.y - me.pos.y) * 0.7f - e.pos.z * 0.05f;
        if (e.kind == EnemyKind::Carrier) d -= 10;
        if (d < bd) { bd = d; best = &e; }
    }
    float half = s.players() > 1 ? kBoxX * 0.75f : kBoxX;
    float wantLean = 0, wantCrouch = 0;
    if (best) {
        wantLean = clampf((best->pos.x - me.center) / half, -1, 1);
        float sy = clampf(best->pos.y / kBoxY, -1, 1);
        wantCrouch = clampf((0.25f - sy) / 1.25f, 0, 1);
    } else {
        wantLean = std::sin(t_ * 0.4f + player) * 0.5f;
    }
    // dodge enemy shots coming close
    bool danger = false;
    for (const auto& b : s.bolts())
        if (b.enemy && b.pos.z > -25 && std::fabs(b.pos.x - me.pos.x) < 3 && std::fabs(b.pos.y - me.pos.y) < 3) danger = true;
    lean_ = approach(lean_, wantLean, 2.5f, dt);
    crouch_ = approach(crouch_, wantCrouch, 2.5f, dt);
    in.lean = lean_;
    in.crouch = crouch_;

    // timers
    fireWait_ -= dt;
    sweepCool_ -= dt;
    shieldCool_ -= dt;
    missileCool_ -= dt;
    runCool_ -= dt;
    hopCool_ -= dt;
    auto punchCurve = [](float pt) {  // 0..0.45 s: out, hold, back
        if (pt < 0) return 0.0f;
        if (pt < 0.12f) return pt / 0.12f;
        if (pt < 0.22f) return 1.0f;
        if (pt < 0.4f) return 1.0f - (pt - 0.22f) / 0.18f;
        return 0.0f;
    };
    bool busy = novaT_ >= 0 || sweepT_ >= 0 || shieldT_ > 0 || missileT_ >= 0;
    // nova when charged and the sky is busy
    if (novaT_ < 0 && me.nova >= 1.0f && ahead >= 5 && !busy) novaT_ = 0;
    if (novaT_ >= 0) {
        novaT_ += dt;
        in.handsUp = novaT_ < 0.35f ? std::min(1.0f, novaT_ / 0.15f) : std::max(0.0f, 1.0f - (novaT_ - 0.35f) / 0.12f);
        if (novaT_ > 0.6f) novaT_ = -1;
        return in;
    }
    // shield when a shot is close
    if (danger && shieldCool_ <= 0 && me.shield > 30 && !busy) {
        shieldT_ = 0.7f;
        shieldCool_ = 3.0f;
    }
    if (shieldT_ > 0) {
        shieldT_ -= dt;
        in.shield = true;
        return in;
    }
    // ion sweep into a crowd at our height
    int band = 0;
    for (const auto& e : s.enemies())
        if (e.pos.z < -8 && e.pos.z > -110 && std::fabs(e.pos.y - me.pos.y) < 4) band++;
    if (sweepT_ < 0 && band >= 3 && sweepCool_ <= 0 && !busy) {
        sweepT_ = 0;
        sweepHand_ = frand() < 0.5f ? 0 : 1;
        sweepCool_ = 4.0f;
    }
    if (sweepT_ >= 0) {
        sweepT_ += dt;
        in.sweepHand = sweepHand_;
        in.sweepT = sweepT_ < 0.12f ? 0.0f : std::min(1.0f, (sweepT_ - 0.12f) / 0.16f);
        if (sweepT_ > 0.45f) sweepT_ = -1;
        return in;
    }
    // missiles: both fists together
    if (missileT_ < 0 && me.missiles >= 3 && ahead >= 3 && missileCool_ <= 0 && !busy) {
        missileT_ = 0;
        missileCool_ = 5.0f;
    }
    if (missileT_ >= 0) {
        missileT_ += dt;
        in.punch[0] = in.punch[1] = punchCurve(missileT_);
        if (missileT_ > 0.45f) missileT_ = -1;
        return in;
    }
    // barrel roll now and then when in danger
    if (danger && hopCool_ <= 0) {
        hopT_ = 0;
        hopDir_ = frand() < 0.5f ? -1.0f : 1.0f;
        hopCool_ = 5.0f;
    }
    if (hopT_ >= 0) {
        hopT_ += dt;
        in.hop = hopDir_ * std::min(1.0f, hopT_ / 0.2f) * 1.6f * std::max(0.0f, 1.0f - std::max(0.0f, hopT_ - 0.5f) / 0.5f);
        if (hopT_ > 1.0f) hopT_ = -1;
    }
    // boost: run a little when the way is clear
    if (runT_ <= 0 && runCool_ <= 0 && ahead <= 2) {
        runT_ = 2.0f;
        runCool_ = 9.0f;
    }
    if (runT_ > 0) {
        runT_ -= dt;
        in.run = true;
    }
    // lasers: alternate punches at whatever is in front
    bool lined = best && std::fabs(best->pos.x - me.pos.x) < 4.0f && std::fabs(best->pos.y - me.pos.y) < 3.5f;
    if (fireWait_ <= 0 && lined) {
        punchT_[nextHand_] = 0;
        nextHand_ ^= 1;
        fireWait_ = 0.3f + frand() * 0.25f;
    }
    for (int h = 0; h < 2; ++h) {
        if (punchT_[h] >= 0) {
            punchT_[h] += dt;
            in.punch[h] = punchCurve(punchT_[h]);
            if (punchT_[h] > 0.45f) punchT_[h] = -1;
        }
    }
    return in;
}

PoseIntent DemoBrain::showMove(int move, float t) {
    PoseIntent in;
    float c = std::fmod(t, 2.4f);
    switch (move) {
        case 0:  // fly: lean side to side, crouch
            in.lean = std::sin(t * 1.6f) * 0.9f;
            in.crouch = std::max(0.0f, std::sin(t * 0.8f + 1.0f)) * 0.8f;
            break;
        case 1:  // bank
            in.armsOut = true;
            in.tilt = std::sin(t * 1.8f);
            break;
        case 2:  // boost
            in.run = true;
            break;
        case 3:  // barrel roll
            in.hop = c < 0.3f ? c / 0.3f * 1.4f : (c < 1.2f ? 1.4f * (1.0f - (c - 0.3f) / 0.9f) : 0.0f);
            if (std::fmod(t, 4.8f) > 2.4f) in.hop = -in.hop;
            break;
        case 4: {  // lasers
            float pt = std::fmod(t, 0.8f);
            int hand = int(t / 0.8f) % 2;
            in.punch[hand] = pt < 0.14f ? pt / 0.14f : (pt < 0.3f ? 1.0f : std::max(0.0f, 1.0f - (pt - 0.3f) / 0.2f));
            break;
        }
        case 5:  // ion sweep
            in.sweepHand = int(t / 2.4f) % 2;
            in.sweepT = c < 0.8f ? 0.0f : std::min(1.0f, (c - 0.8f) / 0.3f);
            if (c > 1.8f) in.sweepHand = -1;
            break;
        case 6: {  // missiles
            float pt = std::fmod(t, 1.6f);
            float p = pt < 0.18f ? pt / 0.18f : (pt < 0.5f ? 1.0f : std::max(0.0f, 1.0f - (pt - 0.5f) / 0.3f));
            in.punch[0] = in.punch[1] = p;
            break;
        }
        case 7:  // shield
            in.shield = c < 1.8f;
            break;
        case 8:  // nova
            in.handsUp = c < 0.25f ? c / 0.25f : (c < 1.2f ? 1.0f : std::max(0.0f, 1.0f - (c - 1.2f) / 0.15f));
            break;
        default: break;
    }
    return in;
}

}  // namespace ns
