#include "audio.h"
#include <algorithm>
#include <cmath>

namespace ns {

namespace {
constexpr float kTwoPi = 6.28318530718f;
inline float midi(float n) { return 440.0f * std::pow(2.0f, (n - 69.0f) / 12.0f); }
}  // namespace

void Audio::play(Sfx s, float volume, float pitch) {
    uint32_t h = head_.load(std::memory_order_relaxed);
    uint32_t next = (h + 1) % kQueue;
    if (next == tail_.load(std::memory_order_acquire)) return;
    qType_[h] = int(s);
    qVol_[h] = volume;
    qPitch_[h] = pitch;
    head_.store(next, std::memory_order_release);
}

float Audio::nextNoise() {
    noise_ ^= noise_ << 13;
    noise_ ^= noise_ >> 17;
    noise_ ^= noise_ << 5;
    return (noise_ & 0xFFFFFF) / float(0x800000) - 1.0f;
}

void Audio::render(float* out, int frames, int sr) {
    const float dt = 1.0f / float(sr);
    while (tail_.load(std::memory_order_relaxed) != head_.load(std::memory_order_acquire)) {
        uint32_t t = tail_.load(std::memory_order_relaxed);
        int type = qType_[t];
        float vol = qVol_[t], pitch = qPitch_[t];
        tail_.store((t + 1) % kQueue, std::memory_order_release);
        Voice* slot = nullptr;
        for (Voice& v : voices_)
            if (v.type < 0) { slot = &v; break; }
        if (!slot) {
            slot = &voices_[0];
            for (Voice& v : voices_)
                if (v.t > slot->t) slot = &v;
        }
        Voice& v = *slot;
        v = Voice();
        v.type = type;
        v.vol = vol;
        v.pitch = pitch;
        v.pan = nextNoise() * 0.4f;
        static const float lens[] = {0.18f, 0.9f, 0.9f, 2.4f, 0.5f, 0.5f, 0.25f, 0.5f, 2.0f, 0.45f, 0.6f, 0.15f, 0.6f, 0.06f, 2.0f, 1.2f, 0.3f};
        v.len = lens[std::min(type, int(Sfx::Count) - 1)];
    }
    float master = master_.load();
    bool music = music_.load() != 0;
    // 112 bpm, 16 steps per bar, 4 bars of chords (Dm - Bb - F - C)
    const float stepLen = 60.0f / 112.0f / 4.0f;
    static const int chords[4][3] = {{50, 53, 57}, {46, 50, 53}, {53, 57, 60}, {48, 52, 55}};
    static const int melody[16] = {62, 65, 69, -1, 74, -1, 72, 69, 65, -1, 67, -1, 69, 62, -1, 60};
    for (int i = 0; i < frames; ++i) {
        float sL = 0, sR = 0;
        for (Voice& v : voices_) {
            if (v.type < 0) continue;
            float t = v.t, x = 0;
            float k = t / v.len;
            switch (Sfx(v.type)) {
                case Sfx::Laser: {
                    // falling square-ish zap
                    float f = (1500.0f * std::exp(-t * 18.0f) + 260.0f) * v.pitch;
                    v.phase += kTwoPi * f * dt;
                    float sq = std::sin(v.phase) + 0.3f * std::sin(v.phase * 3.0f);
                    x = sq * std::exp(-t * 16.0f) * 0.5f;
                    break;
                }
                case Sfx::Missile: {
                    float n = nextNoise();
                    v.lp += (n - v.lp) * (0.05f + 0.25f * (1.0f - k));
                    v.phase += kTwoPi * (180.0f + 500.0f * k) * dt;
                    x = (v.lp * 1.4f + std::sin(v.phase) * 0.15f) * std::sin(std::min(1.0f, k * 6.0f) * 1.57f) * (1.0f - k);
                    break;
                }
                case Sfx::Explosion:
                case Sfx::BigBoom: {
                    bool big = v.type == int(Sfx::BigBoom);
                    float n = nextNoise();
                    v.lp += (n - v.lp) * ((big ? 0.02f : 0.04f) + 0.3f * std::exp(-t * 9.0f));
                    v.lp2 += (v.lp - v.lp2) * 0.06f;
                    v.phase += kTwoPi * ((big ? 38.0f : 60.0f) + 80.0f * std::exp(-t * 6.0f)) * v.pitch * dt;
                    float env = std::exp(-t * (big ? 1.4f : 4.0f));
                    x = (v.lp * 1.6f + v.lp2 * 1.8f) * env + std::sin(v.phase) * env * (big ? 1.0f : 0.6f);
                    break;
                }
                case Sfx::Hit: {
                    float n = nextNoise();
                    v.lp += (n - v.lp) * 0.3f;
                    v.phase += kTwoPi * (120.0f - 60.0f * k) * dt;
                    x = (v.lp * 0.8f + std::sin(v.phase) * 0.8f) * std::exp(-t * 7.0f);
                    break;
                }
                case Sfx::ShieldUp:
                case Sfx::ShieldHit: {
                    bool up = v.type == int(Sfx::ShieldUp);
                    float f = up ? 300.0f + 900.0f * k : 900.0f - 300.0f * k;
                    v.phase += kTwoPi * f * dt;
                    v.phase2 += kTwoPi * f * 1.5f * dt;
                    x = (std::sin(v.phase) + 0.5f * std::sin(v.phase2)) * std::sin(std::min(1.0f, k) * 3.14159f) * 0.35f;
                    break;
                }
                case Sfx::Sweep:
                case Sfx::Swoosh: {
                    float n = nextNoise();
                    float f = (v.type == int(Sfx::Sweep) ? 600.0f + 3800.0f * k : 900.0f + 2600.0f * std::sin(std::min(1.0f, k) * 3.14159f)) * v.pitch;
                    float a = 1.0f - std::exp(-kTwoPi * f * dt);
                    v.lp += (n - v.lp) * a;
                    v.bp += (v.lp - v.bp) * a * 0.5f;
                    v.phase += kTwoPi * (220.0f + 660.0f * k) * dt;
                    float env = std::sin(std::min(1.0f, k) * 3.14159f);
                    x = ((v.lp - v.bp) * 1.4f + (v.type == int(Sfx::Sweep) ? std::sin(v.phase) * 0.25f : 0.0f)) * env;
                    break;
                }
                case Sfx::Nova: {
                    // rising whoosh into a deep boom
                    float n = nextNoise();
                    v.lp += (n - v.lp) * (0.02f + 0.2f * std::exp(-t * 2.0f));
                    v.phase += kTwoPi * (30.0f + 120.0f * std::exp(-t * 1.5f)) * dt;
                    v.phase2 += kTwoPi * (400.0f + 1200.0f * std::exp(-t * 3.0f)) * dt;
                    float env = std::exp(-t * 1.2f);
                    x = (v.lp * 1.5f + std::sin(v.phase) * 1.2f + std::sin(v.phase2) * 0.2f * std::exp(-t * 4.0f)) * env;
                    break;
                }
                case Sfx::Roll: {
                    float n = nextNoise();
                    float f = 500.0f + 2000.0f * std::sin(k * 3.14159f);
                    float a = 1.0f - std::exp(-kTwoPi * f * dt);
                    v.lp += (n - v.lp) * a;
                    x = v.lp * std::sin(k * 3.14159f) * 0.8f;
                    break;
                }
                case Sfx::Combo:
                case Sfx::Win: {
                    int step = int(t / (v.type == int(Sfx::Win) ? 0.14f : 0.07f));
                    static const float arp[] = {0, 3, 7, 10, 12, 15, 19};
                    float note = 69.0f + arp[std::min(step, 6)] + (v.pitch - 1.0f) * 12.0f;
                    float f = midi(note);
                    v.phase += kTwoPi * f * dt;
                    v.phase2 += kTwoPi * f * 2.0f * dt;
                    float st = std::fmod(t, v.type == int(Sfx::Win) ? 0.14f : 0.07f);
                    float env = std::exp(-st * 9.0f) * (1.0f - k);
                    x = (std::sin(v.phase) * 0.6f + std::sin(v.phase2) * 0.25f) * env * 0.7f;
                    break;
                }
                case Sfx::Warn: {
                    v.phase += kTwoPi * (std::fmod(t, 0.4f) < 0.2f ? 660.0f : 520.0f) * dt;
                    x = (std::sin(v.phase) > 0 ? 0.25f : -0.25f) * (1.0f - k);
                    break;
                }
                case Sfx::Tick:
                case Sfx::Go: {
                    float f = v.type == int(Sfx::Go) ? 1046.5f : 784.0f;
                    v.phase += kTwoPi * f * dt;
                    x = (std::sin(v.phase) + 0.3f * std::sin(v.phase * 2.0f)) * std::exp(-t * (v.type == int(Sfx::Go) ? 5.0f : 18.0f)) * 0.55f;
                    break;
                }
                case Sfx::Click: {
                    v.phase += kTwoPi * 1400.0f * dt;
                    x = std::sin(v.phase) * std::exp(-t * 80.0f) * 0.5f;
                    break;
                }
                default: break;
            }
            x *= v.vol;
            sL += x * (1.0f - v.pan) * 0.7f;
            sR += x * (1.0f + v.pan) * 0.7f;
            v.t += dt;
            if (v.t >= v.len) v.type = -1;
        }
        // ---- music
        float target = music ? 1.0f : 0.0f;
        musicGain_ += (target - musicGain_) * 0.00005f;
        if (musicGain_ > 0.001f) {
            musicTime_ += dt;
            int step = int(musicTime_ / stepLen);
            int bar = (step / 16) % 4;
            int s16 = step % 16;
            if (step != lastStep_) {
                lastStep_ = step;
                if (s16 % 4 == 0) kickEnv_ = 1.0f, kickPhase_ = 0;
                if (s16 % 2 == 1) hatEnv_ = 0.6f;
                int m = melody[s16];
                if (m > 0 && (bar % 2 == 0 || s16 < 8)) {
                    pluckEnv_ = 1.0f;
                    pluckFreq_ = midi(float(m - (bar == 1 ? 4 : 0)));
                }
            }
            float pad = 0;
            for (int c = 0; c < 3; ++c) {
                float f = midi(float(chords[bar][c]));
                padPhase_[c] += kTwoPi * f * dt;
                if (padPhase_[c] > kTwoPi) padPhase_[c] -= kTwoPi;
                // soft saw approximation
                pad += std::sin(padPhase_[c]) * 0.6f + std::sin(padPhase_[c] * 2.0f) * 0.2f + std::sin(padPhase_[c] * 3.0f) * 0.08f;
            }
            padLp_ += (pad - padLp_) * 0.08f;
            pluckPhase_ += kTwoPi * pluckFreq_ * dt;
            pluckEnv_ *= 0.99985f;
            float pl = std::sin(pluckPhase_ + std::sin(pluckPhase_ * 2.0f) * pluckEnv_ * 1.5f) * pluckEnv_ * pluckEnv_;
            kickPhase_ += kTwoPi * (50.0f + 90.0f * kickEnv_ * kickEnv_) * dt;
            kickEnv_ *= 0.9993f;
            float kick = std::sin(kickPhase_) * kickEnv_ * kickEnv_;
            float n = nextNoise();
            float hp = n - hatPrev_;
            hatPrev_ = n;
            hatEnv_ *= 0.9985f;
            float hat = hp * hatEnv_ * hatEnv_ * 0.12f;
            float mus = (padLp_ * 0.05f + pl * 0.12f + kick * 0.35f + hat) * musicGain_;
            sL += mus;
            sR += mus;
        }
        float l = std::tanh(sL * master), r = std::tanh(sR * master);
        out[i * 2] = l;
        out[i * 2 + 1] = r;
    }
}

}  // namespace ns
