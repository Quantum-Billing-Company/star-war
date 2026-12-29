// Procedural sound: lasers, missiles, explosions, the shield, the ion sweep,
// the nova, hits, chimes and a space synth groove.
// The game thread queues sounds; the platform's audio thread calls render().
#pragma once
#include <atomic>
#include <cstdint>

namespace ns {

enum class Sfx : int { Laser = 0, Missile, Explosion, BigBoom, Hit, ShieldUp, ShieldHit, Sweep, Nova, Roll, Combo, Tick, Go, Click, Win, Warn, Swoosh, Count };

class Audio {
public:
    void play(Sfx s, float volume = 1.0f, float pitch = 1.0f);
    void setMasterVolume(float v) { master_ = v; }
    void setMusic(bool on) { music_ = on ? 1 : 0; }
    void render(float* out, int frames, int sampleRate);

private:
    std::atomic<float> master_{0.8f};
    std::atomic<int> music_{0};
    static constexpr int kQueue = 64;
    std::atomic<uint32_t> head_{0}, tail_{0};
    int qType_[kQueue];
    float qVol_[kQueue], qPitch_[kQueue];
    struct Voice {
        int type = -1;
        float t = 0, vol = 0, len = 0, pitch = 1;
        float lp = 0, lp2 = 0, bp = 0, phase = 0, phase2 = 0;
        float pan = 0;
    };
    Voice voices_[24];
    uint32_t noise_ = 22222;
    float nextNoise();
    // music
    double musicTime_ = 0;
    float musicGain_ = 0;
    float padPhase_[4] = {0, 0, 0, 0};
    float pluckEnv_ = 0, pluckPhase_ = 0, pluckFreq_ = 440;
    float kickEnv_ = 0, kickPhase_ = 0, hatEnv_ = 0, hatPrev_ = 0;
    int lastStep_ = -1;
    float padLp_ = 0;
};

}  // namespace ns
