// Reads the player's moves from their tracked body: where to fly and which
// weapon to fire.
//
//   Fly          lean or step left/right; crouch to dive, stand tall to climb
//   Bank         arms out like wings, tilt them to turn hard
//   Boost        run in place
//   Barrel roll  quick hop to one side
//   Lasers       punch forward (either hand); keep a fist forward to keep firing
//   Ion sweep    swipe one arm across the body
//   Missiles     push both hands forward together
//   Shield       cross the forearms in front of the chest
//   Nova         both hands up high, then pull them down hard
//
// Everything is measured against the player's own standing pose, taken in the
// first moments they are seen (calibration), and scaled by their shoulder
// width, so tall and short players and near and far players feel the same.
#pragma once
#include "tracking.h"

namespace ns {

struct PilotInput {
    float steerX = 0, steerY = 0;  // -1..1, where in the flight box to be
    float bank = 0;                // -1..1, positive turns right
    bool boost = false;
    int roll = 0;                  // -1 / +1 the frame a barrel roll starts
    int lasers = 0;                // laser volleys asked for this frame
    bool laserHold = false;        // a fist held forward
    int sweep = 0;                 // -1 / +1 the frame an ion sweep starts
    bool missiles = false;
    bool shield = false;           // held
    bool nova = false;
    bool handsUp = false;          // both hands above the head right now
    bool armsOut = false;
    float handsUpTime = 0;
};

// Tunable thresholds, in shoulder widths (sw) and torso lengths (tl).
struct PilotTuning {
    float steerRange = 1.1f;     // sw of body shift for a full turn
    float steerDead = 0.06f;
    float crouchRange = 0.42f;   // tl of shoulder drop for a full dive
    float climbRange = 0.10f;    // tl of rise above standing for a full climb
    float punchOn = 1.0f;        // wrist this far in front of the shoulder (sw)
    float punchFrom = 0.6f;      // ... having been closer than this just before
    float punchSpeed2D = 3.2f;   // sw/s, the picture-only punch
    float sweepSpeed = 4.5f;     // sw/s of sideways wrist speed
    float rollSpeed = 4.2f;      // sw/s of sideways hip speed
    float runEnergy = 1.6f;      // tl/s of knee motion
};

class Pilot {
public:
    void reset();
    // Watches the standing pose; returns true once calibrated.
    bool calibrate(const StageBody& b, float dt);
    float calibrationProgress() const { return calib_ / kCalibTime; }
    bool calibrated() const { return calibrated_; }
    PilotInput update(const StageBody& b, bool tracked, float dt);
    PilotTuning tuning;
    float shoulderWidth() const { return sw0_; }

    static constexpr float kCalibTime = 1.2f;

private:
    struct Hand {
        float fwdHist[16] = {0};
        float tHist[16] = {0};
        int n = 0;
        vec2 prev;
        float speed = 0;     // 2D, sw/s
        vec2 vel;
        float cool = 0;      // between punches
        float holdT = 0;     // fist forward, for auto fire
        float lastPunch = -10;
        float crossT = -10;  // last time the wrist crossed the body's middle
        int lastSide = 0;
        bool init = false;
    };
    bool calibrated_ = false;
    float calib_ = 0;
    float sumCx_ = 0, sumShY_ = 0, sumSw_ = 0, sumTl_ = 0;
    int nSamples_ = 0;
    float cx0_ = 0, shY0_ = 0, sw0_ = 0.17f, tl0_ = 0.3f;
    float time_ = 0;
    Hand hands_[2];
    float hipPrev_ = 0, hipVel_ = 0;
    bool hipInit_ = false;
    float rollCool_ = 0, sweepCool_ = 0, missileCool_ = 0;
    float kneePrev_ = 0, runEnergy_ = 0, runHold_ = 0;
    bool kneeInit_ = false;
    float shieldT_ = 0;
    float raisedT_ = 0, sinceRaised_ = 10;
    bool novaArmed_ = false;
};

}  // namespace ns
